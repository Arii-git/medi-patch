#include "battery.h"

#include "pins.h"

namespace battery {
namespace {
// Resting LiPo discharge curve, mV -> % (approximate, single cell).
struct Point { uint16_t mv; uint8_t pct; };
constexpr Point kCurve[] = {
    {4200, 100}, {4150, 95}, {4110, 90}, {4080, 85}, {4020, 80}, {3980, 70},
    {3950, 60},  {3910, 50}, {3870, 40}, {3850, 30}, {3820, 20}, {3790, 15},
    {3750, 10},  {3700, 5},  {3600, 2},  {3300, 0},
};
}  // namespace

void begin() {
  analogSetPinAttenuation(PIN_BATT_SENSE, ADC_11db);
}

uint16_t read_mv() {
  uint32_t sum = 0;
  for (int i = 0; i < 16; ++i) sum += analogReadMilliVolts(PIN_BATT_SENSE);
  return static_cast<uint16_t>((sum / 16) * 2);
}

uint8_t percent(uint16_t mv) {
  if (mv >= kCurve[0].mv) return 100;
  for (size_t i = 1; i < sizeof kCurve / sizeof kCurve[0]; ++i) {
    if (mv >= kCurve[i].mv) {
      const Point& hi = kCurve[i - 1];
      const Point& lo = kCurve[i];
      return static_cast<uint8_t>(lo.pct + (mv - lo.mv) * (hi.pct - lo.pct) / (hi.mv - lo.mv));
    }
  }
  return 0;
}

}  // namespace battery
