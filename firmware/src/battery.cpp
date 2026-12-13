#include "battery.h"

#include "pins.h"

#if defined(CONFIG_IDF_TARGET_ESP32C3)
#include "soc/usb_serial_jtag_reg.h"
#endif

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

namespace {
constexpr int kWin = 8;          // seconds of history
uint16_t s_hist[kWin] = {0};
int s_n = 0, s_i = 0;
uint32_t s_last_frame = 0xFFFFFFFF;
uint8_t s_usb_hold = 0;

// A USB host sends a start-of-frame every 1 ms; the USB Serial/JTAG block
// counts them. If the count moved since last second, a host is attached.
bool usb_host_present() {
#if defined(CONFIG_IDF_TARGET_ESP32C3)
  const uint32_t f = REG_READ(USB_SERIAL_JTAG_FRAM_NUM_REG) & USB_SERIAL_JTAG_SOF_FRAME_INDEX;
  const bool moved = (s_last_frame != 0xFFFFFFFF) && (f != s_last_frame);
  s_last_frame = f;
  if (moved) s_usb_hold = 3;           // keep "USB" for 3 s to ride over a glitch
  else if (s_usb_hold) --s_usb_hold;
  return s_usb_hold > 0;
#else
  return false;
#endif
}
}  // namespace

State update(uint16_t mv) {
  s_hist[s_i] = mv;
  s_i = (s_i + 1) % kWin;
  if (s_n < kWin) ++s_n;
  uint16_t lo = 0xFFFF, hi = 0;
  uint32_t sum = 0;
  for (int k = 0; k < s_n; ++k) {
    lo = min(lo, s_hist[k]);
    hi = max(hi, s_hist[k]);
    sum += s_hist[k];
  }
  State st{};
  st.usb = usb_host_present();
  st.mv = static_cast<uint16_t>(sum / s_n);      // 8 s average: no more jumping %
  st.pct = percent(st.mv);
  // A real cell changes by a few mV per second. A swing of more than 150 mV,
  // or more than 4.30 V, on USB means the charger is feeding an empty BAT+.
  st.no_battery = st.usb && s_n >= 3 && (hi - lo > 150 || hi > 4300);
  if (!st.usb && (st.mv < 2500 || st.mv > 4500)) st.no_battery = true;  // divider not wired
  st.charging = st.usb && !st.no_battery && st.mv < 4150;
  return st;
}

}  // namespace battery
