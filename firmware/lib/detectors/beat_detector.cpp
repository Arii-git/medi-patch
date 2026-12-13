#include "beat_detector.h"

namespace mp {
namespace {
constexpr int32_t kDerivClamp = 4095;       // keeps squares and sums inside u32
constexpr float kFloorDeriv = 30.0f;        // counts per 2 samples: below this is noise
constexpr uint32_t kMaxRrMs = 2000;         // longer gaps (30 bpm) restart the RR average
constexpr uint32_t kNoBeatMs = 5000;
}  // namespace

BeatDetector::BeatDetector(uint16_t fs_hz) { reset(fs_hz); }

void BeatDetector::reset(uint16_t fs_hz) {
  if (fs_hz < 50) fs_hz = 50;
  if (fs_hz > 800) fs_hz = 800;
  fs_ = fs_hz;
  ma_len_ = (fs_ + 25) / 50;
  if (ma_len_ < 1) ma_len_ = 1;
  if (ma_len_ > kMaBuf) ma_len_ = kMaBuf;
  mwi_len_ = (fs_ * 15 + 50) / 100;
  if (mwi_len_ < 1) mwi_len_ = 1;
  if (mwi_len_ > kMwiBuf) mwi_len_ = kMwiBuf;
  refractory_ = fs_ / 4;
  learn_end_ = 2u * fs_;

  for (int i = 0; i < kMaBuf; ++i) ma_ring_[i] = 0;
  for (int i = 0; i < kMwiBuf; ++i) mwi_ring_[i] = 0;
  ma_idx_ = 0;
  ma_sum_ = 0;
  ma_prev_[0] = ma_prev_[1] = 0;
  mwi_idx_ = 0;
  mwi_sum_ = 0;
  primed_ = false;
  n_ = 0;
  spki_ = npki_ = learn_max_ = learn_sum_ = 0.0f;
  learn_cnt_ = 0;
  y1_ = y2_ = 0.0f;
  in_qrs_ = false;
  hump_max_ = 0.0f;
  have_beat_ = false;
  last_beat_ = 0;
  last_decay_ = 0;
  for (int i = 0; i < kRr; ++i) rr_[i] = 0;
  rr_cnt_ = rr_idx_ = 0;
  beats_ = 0;
}

bool BeatDetector::push(int16_t x) {
  if (!primed_) {
    // Start the filters from the first sample, not from zero, so the DC step
    // does not look like a giant QRS during learning.
    for (int i = 0; i < ma_len_; ++i) ma_ring_[i] = x;
    ma_sum_ = static_cast<int32_t>(x) * ma_len_;
    ma_prev_[0] = ma_prev_[1] = ma_sum_;
    primed_ = true;
  }
  ++n_;

  // Moving average (as a sum of ma_len_ samples).
  ma_sum_ += x - ma_ring_[ma_idx_];
  ma_ring_[ma_idx_] = x;
  if (++ma_idx_ >= ma_len_) ma_idx_ = 0;

  // Derivative over two samples, back in counts, then square.
  int32_t d = (ma_sum_ - ma_prev_[1]) / ma_len_;
  ma_prev_[1] = ma_prev_[0];
  ma_prev_[0] = ma_sum_;
  if (d > kDerivClamp) d = kDerivClamp;
  if (d < -kDerivClamp) d = -kDerivClamp;
  const uint32_t sq = static_cast<uint32_t>(d * d);

  // 150 ms moving-window integration.
  mwi_sum_ += sq - mwi_ring_[mwi_idx_];
  mwi_ring_[mwi_idx_] = sq;
  if (++mwi_idx_ >= mwi_len_) mwi_idx_ = 0;
  const float y = static_cast<float>(mwi_sum_);

  bool beat = false;
  if (n_ <= learn_end_) {
    // Learning: the first 2 s set the signal and noise levels.
    if (n_ > static_cast<uint32_t>(mwi_len_ + ma_len_)) {
      if (y > learn_max_) learn_max_ = y;
      learn_sum_ += y;
      ++learn_cnt_;
    }
    if (n_ == learn_end_) {
      spki_ = learn_max_;
      npki_ = learn_cnt_ ? learn_sum_ / static_cast<float>(learn_cnt_) : 0.0f;
      last_decay_ = n_;
    }
  } else {
    const float floor = kFloorDeriv * kFloorDeriv * static_cast<float>(mwi_len_);
    float thr = npki_ + 0.25f * (spki_ - npki_);
    if (thr < floor) thr = floor;

    if (in_qrs_) {
      if (y > hump_max_) hump_max_ = y;
      if (y < thr) {
        in_qrs_ = false;
        spki_ = 0.125f * hump_max_ + 0.875f * spki_;
      }
    } else if (y > thr && (!have_beat_ || n_ - last_beat_ > refractory_)) {
      in_qrs_ = true;
      hump_max_ = y;
      beat = true;
      if (have_beat_) {
        const uint32_t rr = n_ - last_beat_;
        if (rr * 1000u / fs_ <= kMaxRrMs) {
          rr_[rr_idx_] = rr;
          rr_idx_ = (rr_idx_ + 1) % kRr;
          if (rr_cnt_ < kRr) ++rr_cnt_;
        } else {
          rr_cnt_ = rr_idx_ = 0;  // a gap: start the average again
        }
      }
      have_beat_ = true;
      last_beat_ = n_;
      last_decay_ = n_;
      ++beats_;
    } else if (y1_ > y2_ && y1_ >= y && y1_ < thr) {
      // A local maximum that is not a QRS (T wave, motion): noise level.
      npki_ = 0.125f * y1_ + 0.875f * npki_;
    }

    // Search back: no beat for a while means the threshold is too high
    // (signal amplitude dropped, e.g. electrode moved). Lower the signal level.
    uint32_t wait = fs_ + fs_ / 2;  // 1.5 s
    if (rr_cnt_ > 0) {
      uint32_t sum = 0;
      for (int i = 0; i < rr_cnt_; ++i) sum += rr_[i];
      const uint32_t w = (sum / rr_cnt_) * 5 / 3;
      if (w > wait) wait = w;
    }
    if (!in_qrs_ && n_ - last_decay_ > wait) {
      spki_ *= 0.5f;
      last_decay_ = n_ - wait + fs_ / 2;  // then every 0.5 s
    }
  }
  y2_ = y1_;
  y1_ = y;
  return beat;
}

uint8_t BeatDetector::hr_bpm() const {
  if (!have_beat_ || rr_cnt_ < 2) return 0;
  if ((n_ - last_beat_) * 1000ull / fs_ > kNoBeatMs) return 0;
  uint32_t sum = 0;
  for (int i = 0; i < rr_cnt_; ++i) sum += rr_[i];
  // bpm = 60 * fs / mean_rr, rounded
  const uint32_t bpm = (60u * fs_ * rr_cnt_ + sum / 2) / sum;
  return bpm > 255 ? 255 : static_cast<uint8_t>(bpm);
}

}  // namespace mp
