// Medi Patch - on-patch QRS / heart-rate detector. Portable C++, unit tested
// on the host against synth_ecg.
//
// A light Pan-Tompkins: moving average of fs/50 samples (a notch at 50 Hz and
// its harmonics, plus low-pass), derivative, square, 150 ms moving-window
// integration, then an adaptive threshold between the running signal and noise
// peak levels, with a 250 ms refractory period. A beat is timed at the rising
// threshold crossing, which is consistent from beat to beat.
// hr = 60000 / mean of the last 4 RR intervals; 0 if no beat for 5 s.
// All arithmetic up to the integrator is integer (the ESP32-C3 has no FPU).
#pragma once
#include <stdint.h>

namespace mp {

class BeatDetector {
 public:
  explicit BeatDetector(uint16_t fs_hz = 250);

  // Restart, optionally at a new sample rate (125..500 Hz).
  void reset(uint16_t fs_hz);
  void reset() { reset(fs_); }

  // One ECG sample in ADC counts. Returns true when a beat is detected.
  bool push(int16_t counts);

  // 0 = no valid rate (learning, fewer than 2 RR, or no beat for 5 s).
  uint8_t hr_bpm() const;
  uint32_t beats() const { return beats_; }

 private:
  static constexpr int kMaBuf = 16;
  static constexpr int kMwiBuf = 128;
  static constexpr int kRr = 4;

  uint16_t fs_;
  int ma_len_;
  int mwi_len_;
  uint32_t refractory_;   // samples
  uint32_t learn_end_;    // sample index where learning ends

  int16_t ma_ring_[kMaBuf];
  int ma_idx_;
  int32_t ma_sum_;
  int32_t ma_prev_[2];    // MA sums one and two samples ago
  uint32_t mwi_ring_[kMwiBuf];
  int mwi_idx_;
  uint32_t mwi_sum_;
  bool primed_;

  uint32_t n_;            // samples since reset
  float spki_, npki_, learn_max_, learn_sum_;
  uint32_t learn_cnt_;
  float y1_, y2_;         // previous integrator outputs (noise peak search)
  bool in_qrs_;
  float hump_max_;
  bool have_beat_;
  uint32_t last_beat_;
  uint32_t last_decay_;
  uint32_t rr_[kRr];      // samples
  int rr_cnt_, rr_idx_;
  uint32_t beats_;
};

}  // namespace mp
