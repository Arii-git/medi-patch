// Medi Patch - on-patch fall detection. Portable C++, unit tested on the host.
//
// A fall is: an impact (|a| > 2.5 g), then within 3 s the wearer becomes still
// (|a| within 0.8..1.2 g and |gyro| < 30 deg/s) and stays still for 2 s while
// lying (tilt > 60 degrees). The event then stays latched until acknowledged
// (control 0x0B) or 60 s pass, so a host that reconnects late still sees it.
//
// The tilt used for the decision is taken from the accelerometer averaged over
// the still window, not from the complementary filter: once the wearer is still
// the accelerometer is exact, while the gyro may have saturated during the fall.
// Runs at the IMU rate (one reading per ECG packet, 25 Hz at 250 Hz).
#pragma once
#include <stdint.h>

namespace mp {

class FallDetector {
 public:
  struct Config {
    float impact_mg = 2500.0f;
    float still_min_mg = 800.0f;
    float still_max_mg = 1200.0f;
    float still_gyro_dps = 30.0f;
    uint32_t still_start_window_ms = 3000;  // stillness must start within this after impact
    uint32_t still_hold_ms = 2000;
    float lying_tilt_deg = 60.0f;
    uint32_t latch_ms = 60000;
  };

  FallDetector() = default;
  explicit FallDetector(const Config& c) : cfg_(c) {}

  void reset();
  // accel in mg, gyro in deg/s (body frame, +Y towards the head).
  // Returns true on the update that latches a new fall.
  bool update(uint32_t t_ms, float ax, float ay, float az, float gx, float gy, float gz);
  // Latched state; expires latch_ms after the fall even without updates.
  bool latched(uint32_t now_ms) const;
  void ack() { latched_ = false; }

 private:
  enum class Phase : uint8_t { Idle, Impact };
  Config cfg_{};
  Phase phase_ = Phase::Idle;
  uint32_t impact_ms_ = 0;
  bool still_ = false;
  uint32_t still_ms_ = 0;
  float sum_[3] = {0.0f, 0.0f, 0.0f};  // accel summed over the still window
  bool latched_ = false;
  uint32_t latch_ms_ = 0;
};

}  // namespace mp
